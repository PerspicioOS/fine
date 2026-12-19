import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Fine

ApplicationWindow {
    id: win

    readonly property bool maximized: visibility === Window.Maximized
    // Digitando em algum campo: os atalhos de teclado do app ficam desligados
    readonly property bool typing: search.activeFocus || nameDialog.opened || confirmDialog.opened
                                   || placePicker.opened || appPicker.opened || conflictDialog.opened
    readonly property bool inTrash: ops.isInTrash(files.path)

    visible: true
    width: 1040
    height: 660
    minimumWidth: 680
    minimumHeight: 440
    title: "Fine"
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    background: null

    FileModel { id: files }
    Places { id: places }
    FileOperations { id: ops }
    Devices { id: devices }
    Preferences { id: prefs }
    Apps { id: apps }

    // Desfoque do fundo (vidro fosco) feito pelo KWin; cantos acompanham o arredondamento da janela
    WindowBlur {
        id: windowBlur
        window: win
        radius: win.maximized ? 0 : Theme.radius
        onAvailableChanged: Theme.blur = available
    }

    Component.onCompleted: {
        files.showHidden = prefs.showHidden
        if (startPath !== "")
            files.path = startPath
    }

    // Lembra se os arquivos ocultos estavam visíveis
    Connections {
        target: files
        function onShowHiddenChanged() { prefs.showHidden = files.showHidden }
    }

    function zoom(delta) { prefs.iconSize = prefs.iconSize + delta }

    function openDevice(device) {
        if (device.mounted) files.path = device.path
        else devices.mount(device.objectPath)
    }

    // ---------- Ações ----------
    function toggleMaximize() {
        if (maximized) showNormal(); else showMaximized()
    }
    function selectedPaths() { return files.pathsAt(view.selection) }

    function doCopy()  { if (inTrash) return; var p = selectedPaths(); if (p.length) ops.copy(p) }
    function doCut()   { if (inTrash) return; var p = selectedPaths(); if (p.length) ops.cut(p) }
    function doPaste() {
        if (inTrash) { showToast(qsTr("Não é possível colar na lixeira.")); return }
        if (ops.canPaste) ops.paste(files.path)
    }
    function doTrash() { if (inTrash) return; var p = selectedPaths(); if (p.length) ops.trash(p) }

    // ---------- Mover / copiar para outra pasta ----------
    // Soltar itens em cima de uma pasta ou de um lugar da barra lateral
    // 'urls' vem preenchido quando os arquivos foram arrastados de fora (outra janela, outro programa)
    function dropItems(destPath, urls) {
        var external = urls && urls.length > 0
        var paths = external ? ops.pathsFromUrls(urls) : selectedPaths()
        if (paths.length === 0)
            return
        if (ops.isInTrash(destPath)) {              // soltar na Lixeira = enviar para a lixeira
            if (!inTrash) ops.trash(paths)
            return
        }
        if (inTrash) {
            showToast(qsTr("Use \"Restaurar\" para tirar itens da lixeira."))
            return
        }
        var mods = Qt.application.keyboardModifiers | view.dragModifiers
        // Mesmo disco: move. Outro disco (ex.: pendrive): copia. Ctrl força copiar; Shift força mover.
        var copy = (mods & Qt.ControlModifier)
                   || (!(mods & Qt.ShiftModifier) && !ops.sameDevice(paths, destPath))
        if (copy) ops.copyTo(paths, destPath)
        else ops.moveTo(paths, destPath)
    }

    function startPicker(mode) {
        if (inTrash) return
        var p = selectedPaths()
        if (p.length === 0) return
        var list = []
        var items = places.items
        for (var i = 0; i < items.length; ++i)
            if (!ops.isInTrash(items[i].path))
                list.push({ name: items[i].name, icon: items[i].icon, path: items[i].path })
        var devs = devices.items
        for (var j = 0; j < devs.length; ++j)
            if (devs[j].mounted)
                list.push({ name: devs[j].name, icon: devs[j].icon, path: devs[j].path })
        placePicker.mode = mode
        placePicker.paths = p
        var what = p.length === 1 ? "«" + files.nameAt(view.selection[0]) + "»" : qsTr("%1 itens").arg(p.length)
        placePicker.openWith(mode === "move" ? qsTr("Mover %1 para…").arg(what)
                             : mode === "extract" ? qsTr("Extrair %1 para…").arg(what)
                                                  : qsTr("Copiar %1 para…").arg(what), list)
    }

    // Lixeira
    function doRestore() { var p = selectedPaths(); if (p.length) ops.restore(p) }
    function askDelete() {
        var p = selectedPaths()
        if (p.length === 0) return
        confirmDialog.mode = "delete"
        confirmDialog.paths = p
        var msg = p.length === 1
            ? qsTr("«%1» será excluído para sempre. Isso não pode ser desfeito.")
                  .arg(files.nameAt(view.selection[0]))
            : qsTr("%1 itens serão excluídos para sempre. Isso não pode ser desfeito.").arg(p.length)
        confirmDialog.openWith(qsTr("Excluir permanentemente?"), msg, qsTr("Excluir"))
    }
    function askEmpty() {
        if (files.count === 0) { showToast(qsTr("A lixeira já está vazia.")); return }
        confirmDialog.mode = "empty"
        confirmDialog.openWith(qsTr("Esvaziar a lixeira?"),
            qsTr("Todos os itens da lixeira serão excluídos para sempre. Isso não pode ser desfeito."),
            qsTr("Esvaziar"))
    }

    function startRename() {
        if (inTrash || view.selection.length !== 1)
            return
        var row = view.selection[0]
        nameDialog.mode = "rename"
        nameDialog.target = files.pathsAt([row])[0]
        nameDialog.openWith(qsTr("Renomear"), files.nameAt(row), qsTr("Renomear"), files.isDirAt(row))
    }
    // Novo arquivo (txt, md, odt, ods, odp, docx, xlsx): cria, seleciona e já pede o nome
    function newFile(kind) {
        if (inTrash) return
        var path = ops.createFile(files.path, kind)
        if (path === "") return
        files.refresh()
        var row = files.indexOfPath(path)
        if (row >= 0) {
            view.selectOnly(row)
            startRename()
        }
    }

    // Abrir com…
    property var openWithList: []
    property bool menuSingleFile: false
    property bool menuSingleArchive: false
    function prepareItemMenu() {
        var p = selectedPaths()
        var single = p.length === 1
        menuSingleFile = single && !files.isDirAt(view.selection[0])
        menuSingleArchive = single && ops.isArchive(p[0])
        openWithList = menuSingleFile ? apps.appsFor(p[0]) : []
    }
    function openWithApp(appId) {
        var p = selectedPaths()
        if (p.length === 1 && !apps.openWith(p, appId, false))
            showToast(qsTr("Não foi possível abrir com esse aplicativo."))
    }
    function chooseOtherApp() {
        var p = selectedPaths()
        if (p.length !== 1) return
        appPicker.paths = p
        appPicker.openWith(files.nameAt(view.selection[0]), apps.allApps())
    }

    // Extrair / compactar
    function extractHere() {
        var p = selectedPaths()
        if (p.length === 1) ops.extract(p[0], files.path)
    }
    function doCompress() {
        var p = selectedPaths()
        if (p.length) ops.compress(p)
    }

    function startNewFolder() {
        if (inTrash) return
        nameDialog.mode = "folder"
        nameDialog.openWith(qsTr("Nova pasta"), ops.suggestFolderName(files.path), qsTr("Criar"), true)
    }

    function showToast(message) {
        toastText.text = message
        toast.shown = true
        toastTimer.restart()
    }

    // ---------- Atalhos ----------
    Shortcut { sequences: ["Alt+Left"];  onActivated: files.goBack() }
    Shortcut { sequences: ["Alt+Right"]; onActivated: files.goForward() }
    Shortcut { sequences: ["Alt+Up"];    onActivated: files.goUp() }
    Shortcut { sequences: ["Backspace"]; enabled: !win.typing; onActivated: files.goUp() }
    Shortcut { sequences: ["Return", "Enter"]; enabled: !win.typing && view.selection.length === 1
               onActivated: files.open(view.selection[0]) }
    Shortcut { sequences: ["F5"];            onActivated: files.refresh() }
    Shortcut { sequences: ["Ctrl+F"];        onActivated: search.forceActiveFocus() }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; onActivated: win.zoom(8) }
    Shortcut { sequences: ["Ctrl+-"];            onActivated: win.zoom(-8) }
    Shortcut { sequences: ["Ctrl+0"];            onActivated: prefs.iconSize = 60 }
    Shortcut { sequences: ["Ctrl+H"];        onActivated: files.showHidden = !files.showHidden }
    Shortcut { sequences: ["Escape"]; enabled: !nameDialog.opened && !confirmDialog.opened
               onActivated: { search.text = ""; view.forceActiveFocus(); view.clearSelection() } }

    Shortcut { sequences: ["Ctrl+C"];        enabled: !win.typing; onActivated: win.doCopy() }
    Shortcut { sequences: ["Ctrl+X"];        enabled: !win.typing; onActivated: win.doCut() }
    Shortcut { sequences: ["Ctrl+V"];        enabled: !win.typing; onActivated: win.doPaste() }
    Shortcut { sequences: ["Ctrl+A"];        enabled: !win.typing; onActivated: view.selectAll() }
    Shortcut { sequences: ["Delete"];        enabled: !win.typing
               onActivated: win.inTrash ? win.askDelete() : win.doTrash() }
    Shortcut { sequences: ["F2"];            enabled: !win.typing; onActivated: win.startRename() }
    Shortcut { sequences: ["Ctrl+Shift+N"];  enabled: !win.typing; onActivated: win.startNewFolder() }

    // ---------- Pendrives e discos ----------
    Connections {
        target: devices
        function onMountReady(mountPoint) { files.path = mountPoint }
        function onErrorOccurred(message) { win.showToast(message) }
        function onNotice(message) { win.showToast(message) }
    }

    // ---------- Reações às operações ----------
    Connections {
        target: ops
        function onErrorOccurred(message) { win.showToast(message) }
        function onNotice(message) { win.showToast(message) }
        function onConflict(name, destDir, isDir, isExtract, canApplyAll) {
            conflictDialog.ask(name, destDir, isDir, isExtract, canApplyAll)
        }
        function onFinished(created) {
            files.refresh()
            if (created.length > 0) {
                var rows = []
                for (var i = 0; i < created.length; ++i) {
                    var r = files.indexOfPath(created[i])
                    if (r >= 0) rows.push(r)
                }
                if (rows.length > 0) { view.selection = rows; view.anchorRow = rows[0] }
            }
        }
    }

    // ---------- Menus de clique direito ----------
    FineMenu {
        id: itemMenu
        onAboutToShow: win.prepareItemMenu()

        FineMenuItem { text: qsTr("Abrir");    enabled: view.selection.length === 1
                       onTriggered: files.open(view.selection[0]) }

        Menu {
            id: openWithMenu
            title: qsTr("Abrir com")
            padding: 6
            delegate: FineMenuItem {}
            enabled: win.menuSingleFile
            background: Rectangle {
                implicitWidth: 230
                radius: 14
                color: Theme.menuBg
                border.color: Theme.border
            }

            Instantiator {
                model: win.openWithList
                delegate: FineMenuItem {
                    required property var modelData
                    text: modelData.name
                    onTriggered: win.openWithApp(modelData.id)
                }
                onObjectAdded: (index, object) => openWithMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => openWithMenu.removeItem(object)
            }
            FineMenuSeparator { visible: win.openWithList.length > 0 }
            FineMenuItem { text: qsTr("Outro aplicativo…"); onTriggered: win.chooseOtherApp() }
        }

        FineMenuItem { text: qsTr("Renomear"); enabled: view.selection.length === 1
                       onTriggered: win.startRename() }
        FineMenuSeparator {}
        FineMenuItem { text: qsTr("Copiar");   onTriggered: win.doCopy() }
        FineMenuItem { text: qsTr("Recortar"); onTriggered: win.doCut() }
        FineMenuSeparator {}
        FineMenuItem { text: qsTr("Mover para…");  onTriggered: win.startPicker("move") }
        FineMenuItem { text: qsTr("Copiar para…"); onTriggered: win.startPicker("copy") }
        FineMenuSeparator {}
        FineMenuItem { text: qsTr("Extrair aqui");     visible: win.menuSingleArchive
                       onTriggered: win.extractHere() }
        FineMenuItem { text: qsTr("Extrair para…");    visible: win.menuSingleArchive
                       onTriggered: win.startPicker("extract") }
        FineMenuItem { text: qsTr("Compactar"); onTriggered: win.doCompress() }
        FineMenuSeparator {}
        FineMenuItem { text: qsTr("Mover para a lixeira"); onTriggered: win.doTrash() }
    }

    FineMenu {
        id: folderMenu
        FineMenuItem { text: qsTr("Nova pasta"); onTriggered: win.startNewFolder() }

        Menu {
            title: qsTr("Novo arquivo")
            padding: 6
            delegate: FineMenuItem {}
            background: Rectangle {
                implicitWidth: 230
                radius: 14
                color: Theme.menuBg
                border.color: Theme.border
            }
            FineMenuItem { text: qsTr("Nota");         onTriggered: win.newFile("md") }
            FineMenuItem { text: qsTr("Documento");    onTriggered: win.newFile("odt") }
            FineMenuItem { text: qsTr("Planilha");     onTriggered: win.newFile("ods") }
            FineMenuItem { text: qsTr("Apresentação"); onTriggered: win.newFile("odp") }
        }

        FineMenuItem { text: qsTr("Colar"); enabled: ops.canPaste; onTriggered: win.doPaste() }
        FineMenuSeparator {}
        FineMenuItem { text: files.showHidden ? qsTr("Ocultar arquivos ocultos")
                                               : qsTr("Mostrar arquivos ocultos")
                       onTriggered: files.showHidden = !files.showHidden }
    }

    // Menus da lixeira
    FineMenu {
        id: trashItemMenu
        FineMenuItem { text: qsTr("Restaurar"); onTriggered: win.doRestore() }
        FineMenuSeparator {}
        FineMenuItem { text: qsTr("Excluir permanentemente"); onTriggered: win.askDelete() }
    }

    FineMenu {
        id: trashFolderMenu
        FineMenuItem { text: qsTr("Esvaziar lixeira"); enabled: files.count > 0; onTriggered: win.askEmpty() }
        FineMenuSeparator {}
        FineMenuItem { text: files.showHidden ? qsTr("Ocultar arquivos ocultos")
                                              : qsTr("Mostrar arquivos ocultos")
                       onTriggered: files.showHidden = !files.showHidden }
    }

    ConflictDialog {
        id: conflictDialog
        onAnswer: (action, all) => ops.resolveConflict(action, all)
    }

    AppPicker {
        id: appPicker
        onPicked: (appId, makeDefault) => {
            if (!apps.openWith(paths, appId, makeDefault))
                win.showToast(qsTr("Não foi possível abrir com esse aplicativo."))
        }
    }

    PlacePicker {
        id: placePicker
        fileOps: ops
        onPicked: path => {
            if (mode === "move") ops.moveTo(paths, path)
            else if (mode === "extract") ops.extract(paths[0], path)
            else ops.copyTo(paths, path)
        }
    }

    ConfirmDialog {
        id: confirmDialog
        onConfirmed: {
            if (mode === "delete") ops.deletePermanently(paths)
            else if (mode === "empty") ops.emptyTrash()
        }
    }

    NameDialog {
        id: nameDialog
        onSubmitted: value => {
            if (mode === "rename") {
                if (ops.rename(target, value)) {
                    files.refresh()
                    var dir = files.path === "/" ? "" : files.path
                    view.selectOnly(files.indexOfPath(dir + "/" + value))
                }
            } else {
                var created = ops.createFolder(files.path, value)
                if (created !== "") {
                    files.refresh()
                    view.selectOnly(files.indexOfPath(created))
                }
            }
        }
    }

    // Botão redondinho da barra de título (fechar, minimizar, maximizar)
    component WinDot: Rectangle {
        property color dotColor
        signal clicked()
        width: 14; height: 14; radius: 7
        color: dotColor
        opacity: dotHover.hovered ? 1.0 : 0.85
        HoverHandler { id: dotHover }
        TapHandler { onTapped: parent.clicked() }
    }

    // ---------- Janela ----------
    Rectangle {
        id: frame
        anchors.fill: parent
        radius: win.maximized ? 0 : Theme.radius
        color: Theme.windowBg
        border.color: Theme.border
        border.width: 1

        RowLayout {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0

            Sidebar {
                Layout.preferredWidth: 220
                Layout.fillHeight: true
                places: places.items
                devices: devices.items
                currentPath: files.path
                cornerRadius: win.maximized ? 0 : Theme.radius - 1
                onPlaceClicked: path => files.path = path
                onDeviceClicked: device => win.openDevice(device)
                onEjectClicked: objectPath => devices.eject(objectPath)
                onItemsDropped: (path, urls) => win.dropItems(path, urls)
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // Barra superior
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 56

                    DragHandler {
                        target: null
                        onActiveChanged: if (active) win.startSystemMove()
                    }
                    TapHandler { onDoubleTapped: win.toggleMaximize() }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 16
                        spacing: 6

                        ToolbarButton { glyph: "‹"; enabled: files.canGoBack;    onClicked: files.goBack() }
                        ToolbarButton { glyph: "›"; enabled: files.canGoForward; onClicked: files.goForward() }
                        ToolbarButton { glyph: "↑"; enabled: files.canGoUp;      onClicked: files.goUp() }

                        Text {
                            Layout.leftMargin: 8
                            Layout.fillWidth: true
                            text: files.folderName
                            color: Theme.text
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }

                        PillButton {
                            visible: win.inTrash && view.selection.length > 0
                            text: qsTr("Restaurar")
                            onClicked: win.doRestore()
                        }
                        PillButton {
                            visible: win.inTrash
                            enabled: files.count > 0
                            text: qsTr("Esvaziar lixeira")
                            onClicked: win.askEmpty()
                        }

                        TextField {
                            id: search
                            Layout.preferredWidth: 180
                            Layout.minimumWidth: 110
                            Layout.preferredHeight: 34
                            placeholderText: qsTr("Buscar nesta pasta")
                            placeholderTextColor: Theme.subtext
                            color: Theme.text
                            font.pixelSize: 13
                            leftPadding: 14
                            selectByMouse: true
                            background: Rectangle { radius: 17; color: Theme.fieldBg }
                            onTextChanged: files.filter = text

                            Connections {
                                target: files
                                function onFilterChanged() {
                                    if (search.text !== files.filter) search.text = files.filter
                                }
                            }
                        }

                        // Zoom dos ícones (também: Ctrl + roda do mouse, Ctrl + / Ctrl -)
                        FineSlider {
                            visible: win.width >= 820
                            Layout.preferredWidth: 84
                            from: 36
                            to: 144
                            stepSize: 4
                            value: prefs.iconSize
                            onMoved: prefs.iconSize = value
                        }

                        ToolbarButton {
                            glyph: prefs.gridMode ? "☰" : "▦"
                            onClicked: prefs.gridMode = !prefs.gridMode
                        }

                        Row {
                            Layout.leftMargin: 10
                            spacing: 8
                            WinDot { dotColor: "#FEBC2E"; onClicked: win.showMinimized() }
                            WinDot { dotColor: "#28C840"; onClicked: win.toggleMaximize() }
                            WinDot { dotColor: "#FF5F57"; onClicked: win.close() }
                        }
                    }
                }

                FileView {
                    id: view
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    model: files
                    emptyText: win.inTrash ? qsTr("A lixeira está vazia") : qsTr("Esta pasta está vazia")
                    onActivated: row => files.open(row)
                    gridMode: prefs.gridMode
                    iconSize: prefs.iconSize
                    onZoomRequested: delta => win.zoom(delta)
                    onDropRequested: (destPath, urls) => win.dropItems(destPath, urls)
                    onContextRequested: row => {
                        if (win.inTrash) {
                            if (row >= 0) trashItemMenu.popup(); else trashFolderMenu.popup()
                        } else {
                            if (row >= 0) itemMenu.popup(); else folderMenu.popup()
                        }
                    }
                }
            }
        }

        // ---------- Barra de progresso (copiar/mover/lixeira) ----------
        Rectangle {
            id: progressPill
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.horizontalCenterOffset: 110
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            width: 380
            height: 62
            radius: 20
            color: Theme.menuBg
            border.color: Theme.border
            visible: opacity > 0
            opacity: ops.busy ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 150 } }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                anchors.topMargin: 10
                anchors.bottomMargin: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: ops.statusText
                        color: Theme.text
                        font.pixelSize: 13
                        elide: Text.ElideMiddle
                    }
                    Text {
                        text: qsTr("Cancelar")
                        color: Theme.accent
                        font.pixelSize: 13
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: ops.cancel() }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 8
                    radius: 4
                    color: Theme.fieldBg

                    Rectangle {
                        id: bar
                        readonly property bool indeterminate: ops.progress < 0
                        width: indeterminate ? parent.width * 0.3 : parent.width * ops.progress
                        height: parent.height
                        radius: 4
                        color: Theme.accent
                        Behavior on width { enabled: !bar.indeterminate; NumberAnimation { duration: 100 } }

                        SequentialAnimation on x {
                            running: bar.indeterminate && ops.busy
                            loops: Animation.Infinite
                            onRunningChanged: if (!running) bar.x = 0
                            NumberAnimation { from: 0; to: bar.parent.width * 0.7; duration: 700
                                              easing.type: Easing.InOutQuad }
                            NumberAnimation { from: bar.parent.width * 0.7; to: 0; duration: 700
                                              easing.type: Easing.InOutQuad }
                        }
                    }
                }
            }
        }

        // ---------- Aviso (erros e mensagens) ----------
        Rectangle {
            id: toast
            property bool shown: false
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.horizontalCenterOffset: 110
            anchors.bottom: parent.bottom
            anchors.bottomMargin: ops.busy ? 94 : 20
            width: Math.min(toastText.implicitWidth + 40, parent.width - 300)
            height: 46
            radius: 23
            color: Theme.menuBg
            border.color: Theme.border
            visible: opacity > 0
            opacity: shown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 150 } }
            Behavior on anchors.bottomMargin { NumberAnimation { duration: 150 } }

            Text {
                id: toastText
                anchors.centerIn: parent
                width: parent.width - 28
                horizontalAlignment: Text.AlignHCenter
                color: Theme.text
                font.pixelSize: 13
                elide: Text.ElideRight
            }
            Timer { id: toastTimer; interval: 4500; onTriggered: toast.shown = false }
        }
    }

    ResizeHandles {
        anchors.fill: parent
        win: win
        visible: !win.maximized
    }
}
