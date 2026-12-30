import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Fine
import Perspicio.UI

GlassWindow {
    id: win

    // Digitando em algum campo: os atalhos de teclado do app ficam desligados
    readonly property bool typing: search.activeFocus || nameDialog.opened || confirmDialog.opened
                                   || placePicker.opened || appPicker.opened || conflictDialog.opened
                                   || specialDialog.opened || aboutDialog.opened || operationResult.opened || propertiesDialog.opened || location.editing
    readonly property bool modalOpen: nameDialog.opened || confirmDialog.opened || placePicker.opened || appPicker.opened || conflictDialog.opened || specialDialog.opened || aboutDialog.opened || operationResult.opened || propertiesDialog.opened
    readonly property bool inTrash: ops.isInTrash(files.path)

    visible: true
    width: 1040
    height: 660
    minimumWidth: 680
    minimumHeight: 440
    title: "Fine"

    TabManager { id: tabs }
    readonly property FileModel files: tabs.current
    readonly property var tabManager: tabs
    Places { id: places }
    FileOperations { id: ops }
    Devices { id: devices }
    Preferences { id: prefs }
    ThumbnailService { id: thumbnails; enabled: prefs.showThumbnails }
    Apps { id: apps }
    TerminalLauncher { id: terminal }

    Component.onCompleted: {
        files.showHidden = prefs.showHidden
        if (startPath !== "")
            files.path = startPath
        // fine --select: a escolha espera a leitura da pasta, como a de um arquivo recém-criado
        if (startSelection !== "") {
            pendingSelection = [startSelection]
            pendingFolder = files.path
        }
    }

    // Lembra se os arquivos ocultos estavam visíveis
    Connections {
        target: files
        function onShowHiddenChanged() { prefs.showHidden = files.showHidden }
    }

    property bool switchingTab: false
    property bool searchExpanded: false
    function focusSearch() {
        searchExpanded = true
        search.forceActiveFocus()
    }
    function editLocation() {
        searchExpanded = false
        location.edit()
    }
    property int tabGeneration: 0
    function saveTab() {
        var current = view.rememberViewport(view.activeView)
        tabs.saveState({selection: selectedPaths(), anchor: files.pathAt(view.anchorRow),
                        grid: prefs.gridMode ? current : view.gridViewport,
                        list: prefs.gridMode ? view.listViewport : current,
                        pending: pendingSelection, folder: pendingFolder, rename: pendingRename})
    }
    function restoreTab() {
        var state = tabs.state()
        search.text = files.filter
        location.editing = false
        searchExpanded = false
        pendingSelection = state.pending || []
        pendingFolder = state.folder || ""
        pendingRename = state.rename || false
        view.clearSelection()
        view.gridViewport = state.grid || null
        view.listViewport = state.list || null
        if (view.activeView) view.activeView.positionViewAtBeginning()
        var gen = ++tabGeneration
        Qt.callLater(function() {
            if (gen !== tabGeneration) return
            view.selection = files.rowsForPaths(state.selection || [])
            view.anchorRow = files.indexOfPath(state.anchor || "")
            view.restoreViewport(view.activeView, prefs.gridMode ? view.gridViewport : view.listViewport)
            view.forceActiveFocus()
        })
        switchingTab = false
    }
    function switchTab(i) {
        if (i === tabs.index || i < 0 || i >= tabs.count) return
        saveTab(); switchingTab = true; tabs.activate(i); restoreTab()
    }
    function newTab(path) {
        saveTab(); switchingTab = true
        if (tabs.addTab(path)) restoreTab()
        else { switchingTab = false; showToast(qsTr("Não foi possível abrir uma nova aba.")) }
    }
    function closeTab(i) {
        if (tabs.count <= 1) return
        saveTab(); switchingTab = true
        var active = tabs.index === i
        tabs.closeTab(i)
        if (active) restoreTab()
        else switchingTab = false
    }
    function favorite(path) {
        if (!places.toggleFavorite(path)) showToast(qsTr("Não foi possível adicionar esta pasta aos favoritos."))
    }

    function zoom(delta) { prefs.iconSize = prefs.iconSize + delta }

    function openDevice(device) {
        if (device.mounted) files.path = device.path
        else devices.mount(device.objectPath)
    }

    // ---------- Ações ----------
    function selectedPaths() { return files.pathsAt(view.selection) }
    function showProperties() {
        const paths = selectedPaths()
        // The virtual trash view merges volumes; do not imply its local
        // backing directory describes the entire virtual view.
        if (!paths.length && inTrash) return
        propertiesDialog.inspect(paths.length ? paths : [files.path])
    }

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
        placePicker.operationMode = mode
        placePicker.paths = p
        var what = p.length === 1 ? "«" + files.nameAt(view.selection[0]) + "»" : qsTr("%1 itens").arg(p.length)
        placePicker.title = mode === "move" ? qsTr("Mover %1 para…").arg(what)
                         : mode === "extract" ? qsTr("Extrair %1 para…").arg(what)
                                              : qsTr("Copiar %1 para…").arg(what)
        placePicker.folder = files.path
        placePicker.open()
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
    // Creation/rename now wait for the asynchronous snapshot of this folder.
    property var pendingSelection: []
    property string pendingFolder: ""
    property bool pendingRename: false
    function refreshAndSelect(paths, rename) {
        pendingSelection = paths
        pendingFolder = files.path
        pendingRename = rename
        files.refresh()
    }
    Connections {
        target: files
        function onNavigationError(message) { win.showToast(message) }
        function onPathChanged() {
            win.pendingSelection = []
            win.pendingFolder = ""
            win.pendingRename = false
        }
        function onLoadFinished() {
            if (win.pendingFolder !== files.path) return
            var paths = win.pendingSelection
            var rename = win.pendingRename
            win.pendingSelection = []
            win.pendingFolder = ""
            win.pendingRename = false
            if (paths.length === 0) return
            var rows = files.rowsForPaths(paths)
            if (rows.length > 0) {
                view.selection = rows
                view.anchorRow = rows[0]
                view.activeView.positionViewAtIndex(rows[0], prefs.gridMode ? GridView.Contain : ListView.Contain)
                if (rename) win.startRename()
            }
        }
    }

    // Novo arquivo (txt, md, odt, ods, odp, docx, xlsx): cria, seleciona e já pede o nome
    function newFile(kind) {
        if (inTrash) return
        var path = ops.createFile(files.path, kind)
        if (path !== "") refreshAndSelect([path], true)
    }

    // Abrir com…
    property var openWithList: []
    property bool menuSingleFile: false
    property bool menuSingleArchive: false
    property bool menuSingleFolder: false      // uma pasta local selecionada (Abrir no terminal)
    function prepareItemMenu() {
        var p = selectedPaths()
        var single = p.length === 1
        menuSingleFile = single && !files.isDirAt(view.selection[0])
        menuSingleArchive = single && ops.isArchive(p[0])
        menuSingleFolder = single && files.isDirAt(view.selection[0]) && terminal.canOpen(p[0])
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

    // Abrir no terminal (pasta selecionada ou pasta atual)
    function openTerminal(dir) {
        if (inTrash) return
        if (!terminal.open(dir))
            showToast(terminal.errorString)
    }
    function openTerminalSelected() {
        var p = selectedPaths()
        if (p.length === 1) openTerminal(p[0])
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

    function showToast(message) { toast.show(message) }

    // ---------- Atalhos ----------
    Shortcut { sequences: ["Ctrl+L"]; enabled: !win.modalOpen; onActivated: win.editLocation() }
    Shortcut { sequences: ["Ctrl+T"]; enabled: !win.modalOpen; onActivated: win.newTab(files.path) }
    Shortcut { sequences: ["Ctrl+W"]; enabled: !win.modalOpen && tabs.count > 1; onActivated: win.closeTab(tabs.index) }
    Shortcut { sequences: ["Ctrl+Tab"]; enabled: !win.modalOpen; onActivated: win.switchTab((tabs.index + 1) % tabs.count) }
    Shortcut { sequences: ["Ctrl+Shift+Tab"]; enabled: !win.modalOpen; onActivated: win.switchTab((tabs.index + tabs.count - 1) % tabs.count) }
    Shortcut { sequences: ["Ctrl+D"]; enabled: !win.typing && !win.inTrash; onActivated: win.favorite(files.path) }
    Shortcut { sequences: ["Alt+Return", "Alt+Enter"]; enabled: !win.typing && (!win.inTrash || view.selection.length > 0); onActivated: win.showProperties() }
    Shortcut { sequences: ["Alt+Left"]; enabled: !win.modalOpen; onActivated: files.goBack() }
    Shortcut { sequences: ["Alt+Right"]; enabled: !win.modalOpen; onActivated: files.goForward() }
    Shortcut { sequences: ["Alt+Up"]; enabled: !win.modalOpen; onActivated: files.goUp() }
    Shortcut { sequences: ["Backspace"]; enabled: !win.typing; onActivated: files.goUp() }
    Shortcut { sequences: ["Return", "Enter"]; enabled: !win.typing && !view.activeFocus && view.selection.length === 1
               onActivated: files.open(view.selection[0]) }
    Shortcut { sequences: ["F5"]; enabled: !win.modalOpen;            onActivated: files.refresh() }
    Shortcut { sequences: ["Ctrl+F"]; enabled: !win.modalOpen;        onActivated: win.focusSearch() }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; enabled: !win.modalOpen; onActivated: win.zoom(8) }
    Shortcut { sequences: ["Ctrl+-"]; enabled: !win.modalOpen;            onActivated: win.zoom(-8) }
    Shortcut { sequences: ["Ctrl+0"]; enabled: !win.modalOpen;            onActivated: prefs.iconSize = 60 }
    Shortcut { sequences: ["Ctrl+H"]; enabled: !win.modalOpen;        onActivated: files.showHidden = !files.showHidden }
    Shortcut { sequences: ["Escape"]; enabled: !win.modalOpen && !location.editing
               onActivated: { search.text = ""; win.searchExpanded = false; view.forceActiveFocus(); view.clearSelection() } }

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
        function onErrorOccurred(message) {
            if (ops.busy) win.showToast(message)
            else { operationResult.message = message; operationResult.open() }
        }
        function onNotice(message) { win.showToast(message) }
        function onSpecialFile(path, type) { specialDialog.ask(path, type) }
        function onBusyChanged() { if (!ops.busy && specialDialog.opened) { specialDialog.answered = true; specialDialog.close() } }
        function onConflict(name, destDir, isDir, isExtract, canApplyAll) {
            conflictDialog.ask(name, destDir, isDir, isExtract, canApplyAll)
        }
        function onFinished(created) {
            var here = []
            var prefix = files.path === "/" ? "/" : files.path + "/"
            for (var i = 0; i < created.length; ++i)
                if (created[i].startsWith(prefix) && created[i].substring(prefix.length).indexOf("/") < 0) here.push(created[i])
            if (here.length > 0) win.refreshAndSelect(here, false)
            else files.refresh()
        }
    }

    // ---------- Menus de clique direito ----------
    GlassMenu {
        id: itemMenu
        onAboutToShow: win.prepareItemMenu()

        GlassMenuItem { text: qsTr("Abrir");    enabled: view.selection.length === 1
                       onTriggered: files.open(view.selection[0]) }

        GlassMenu {
            id: openWithMenu
            title: qsTr("Abrir com")
            enabled: win.menuSingleFile

            Instantiator {
                model: win.openWithList
                delegate: GlassMenuItem {
                    required property var modelData
                    text: modelData.name
                    onTriggered: win.openWithApp(modelData.id)
                }
                onObjectAdded: (index, object) => openWithMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => openWithMenu.removeItem(object)
            }
            GlassMenuSeparator { visible: win.openWithList.length > 0 }
            GlassMenuItem { text: qsTr("Outro aplicativo…"); onTriggered: win.chooseOtherApp() }
        }

        GlassMenuItem { text: qsTr("Abrir em nova aba"); visible: view.selection.length === 1 && files.isDirAt(view.selection[0])
                        onTriggered: win.newTab(files.pathAt(view.selection[0])) }
        GlassMenuItem { text: qsTr("Alternar favorito"); visible: view.selection.length === 1 && files.isDirAt(view.selection[0])
                        onTriggered: win.favorite(files.pathAt(view.selection[0])) }
        GlassMenuItem { text: qsTr("Abrir no terminal"); visible: win.menuSingleFolder
                        onTriggered: win.openTerminalSelected() }

        GlassMenuItem { text: qsTr("Renomear"); enabled: view.selection.length === 1
                       onTriggered: win.startRename() }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Copiar");   onTriggered: win.doCopy() }
        GlassMenuItem { text: qsTr("Recortar"); onTriggered: win.doCut() }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Mover para…");  onTriggered: win.startPicker("move") }
        GlassMenuItem { text: qsTr("Copiar para…"); onTriggered: win.startPicker("copy") }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Extrair aqui");     visible: win.menuSingleArchive
                       onTriggered: win.extractHere() }
        GlassMenuItem { text: qsTr("Extrair para…");    visible: win.menuSingleArchive
                       onTriggered: win.startPicker("extract") }
        GlassMenuItem { text: qsTr("Compactar"); onTriggered: win.doCompress() }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Mover para a lixeira"); onTriggered: win.doTrash() }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Propriedades"); onTriggered: win.showProperties() }
    }

    GlassMenu {
        id: folderMenu
        GlassMenuItem { text: qsTr("Nova pasta"); onTriggered: win.startNewFolder() }

        GlassMenu {
            title: qsTr("Novo arquivo")
            GlassMenuItem { text: qsTr("Nota");         onTriggered: win.newFile("md") }
            GlassMenuItem { text: qsTr("Documento");    onTriggered: win.newFile("odt") }
            GlassMenuItem { text: qsTr("Planilha");     onTriggered: win.newFile("ods") }
            GlassMenuItem { text: qsTr("Apresentação"); onTriggered: win.newFile("odp") }
        }

        GlassMenuItem { text: qsTr("Colar"); enabled: ops.canPaste; onTriggered: win.doPaste() }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Abrir no terminal"); visible: terminal.canOpen(files.path)
                        onTriggered: win.openTerminal(files.path) }
        GlassMenuItem { text: files.showHidden ? qsTr("Ocultar arquivos ocultos")
                                               : qsTr("Mostrar arquivos ocultos")
                       onTriggered: files.showHidden = !files.showHidden }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Propriedades"); onTriggered: win.showProperties() }
    }

    // Menus da lixeira
    GlassMenu {
        id: trashItemMenu
        GlassMenuItem { text: qsTr("Restaurar"); onTriggered: win.doRestore() }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Excluir permanentemente"); onTriggered: win.askDelete() }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Propriedades"); onTriggered: win.showProperties() }
    }

    GlassMenu {
        id: trashFolderMenu
        GlassMenuItem { text: qsTr("Esvaziar lixeira"); enabled: files.count > 0; onTriggered: win.askEmpty() }
        GlassMenuSeparator {}
        GlassMenuItem { text: files.showHidden ? qsTr("Ocultar arquivos ocultos")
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

    PFileDialog {
        id: placePicker
        objectName: "fineDirectoryPicker"
        mode: PFileDialog.SelectFolder
        property string operationMode
        property var paths: []
        onAccepted: {
            if (operationMode === "move") ops.moveTo(paths, selectedFile)
            else if (operationMode === "extract") ops.extract(paths[0], selectedFile)
            else ops.copyTo(paths, selectedFile)
        }
    }
    SpecialFileDialog {
        id: specialDialog
        objectName: "fineSpecialDialog"
        onAnswer: action => ops.resolveSpecial(action)
    }
    GlassDialog {
        id: operationResult
        objectName: "fineOperationResult"
        property string message
        width: Math.min(580, parent.width - 32)
        contentItem: ColumnLayout {
            spacing: 12
            Text { Layout.fillWidth: true; text: qsTr("Resultado da operação"); color: Theme.text; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(240, Math.max(60, resultText.contentHeight + 16))
                clip: true
                TextArea {
                    id: resultText
                    text: operationResult.message
                    readOnly: true
                    selectByMouse: true
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    color: Theme.text
                    font.pixelSize: Theme.fontBody
                    background: null
                }
            }
            PillButton { Layout.alignment: Qt.AlignRight; text: qsTr("Fechar"); primary: true; onClicked: operationResult.close() }
        }
    }
    PropertiesDialog { id: propertiesDialog; objectName: "fineProperties" }
    GlassDialog {
        id: aboutDialog
        objectName: "fineAbout"
        contentItem: ColumnLayout {
            spacing: 12
            Image { Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: 72; Layout.preferredHeight: 72; source: "qrc:/fine/fine.svg" }
            Text { Layout.alignment: Qt.AlignHCenter; text: "Fine"; color: Theme.text; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold }
            Text { Layout.alignment: Qt.AlignHCenter; text: qsTr("Versão %1").arg(Qt.application.version); color: Theme.subtext; font.pixelSize: Theme.fontBody }
            Text { Layout.alignment: Qt.AlignHCenter; text: qsTr("Gerenciador de arquivos do Perspicio OS"); color: Theme.text; font.pixelSize: Theme.fontBody }
            Text { Layout.alignment: Qt.AlignHCenter; text: qsTr("Licença MIT"); color: Theme.subtext; font.pixelSize: Theme.fontSmall }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 8
                PillButton { text: "GitHub"; onClicked: Qt.openUrlExternally("https://github.com/PerspicioOS/fine") }
                PillButton { text: qsTr("Fechar"); primary: true; onClicked: aboutDialog.close() }
            }
        }
    }
    GlassMenu {
        id: mainMenu
        GlassMenuItem { text: qsTr("Nova aba"); enabled: tabs.count < 32; onTriggered: win.newTab(files.path) }
        GlassMenuItem { text: qsTr("Editar caminho"); onTriggered: win.editLocation() }
        GlassMenuItem { text: qsTr("Buscar nesta pasta"); onTriggered: win.focusSearch() }
        GlassMenuItem { text: qsTr("Restaurar"); visible: win.inTrash && view.selection.length > 0; onTriggered: win.doRestore() }
        GlassMenuItem { text: qsTr("Esvaziar lixeira"); visible: win.inTrash; enabled: files.count > 0; onTriggered: win.askEmpty() }
        GlassMenuItem { text: qsTr("Alternar favorito"); enabled: !win.inTrash; onTriggered: win.favorite(files.path) }
        GlassMenuSeparator {}
        GlassMenu {
            title: qsTr("Ordenar por")
            GlassMenuItem { text: (files.sortKey === 0 ? "✓  " : "    ") + qsTr("Nome"); onTriggered: files.setSort(0, files.descending) }
            GlassMenuItem { text: (files.sortKey === 1 ? "✓  " : "    ") + qsTr("Tamanho"); onTriggered: files.setSort(1, files.descending) }
            GlassMenuItem { text: (files.sortKey === 2 ? "✓  " : "    ") + qsTr("Tipo"); onTriggered: files.setSort(2, files.descending) }
            GlassMenuItem { text: (files.sortKey === 3 ? "✓  " : "    ") + qsTr("Data"); onTriggered: files.setSort(3, files.descending) }
            GlassMenuSeparator {}
            GlassMenuItem { text: (!files.descending ? "✓  " : "    ") + qsTr("Crescente"); onTriggered: files.setSort(files.sortKey, false) }
            GlassMenuItem { text: (files.descending ? "✓  " : "    ") + qsTr("Decrescente"); onTriggered: files.setSort(files.sortKey, true) }
        }
        GlassMenuItem { text: prefs.gridMode ? qsTr("Mostrar em lista") : qsTr("Mostrar em grade"); onTriggered: prefs.gridMode = !prefs.gridMode }
        GlassMenuItem { text: files.showHidden ? qsTr("Ocultar arquivos ocultos") : qsTr("Mostrar arquivos ocultos"); onTriggered: files.showHidden = !files.showHidden }
        GlassMenuItem { objectName: "fineThumbnailToggle"; text: prefs.showThumbnails ? qsTr("Ocultar miniaturas") : qsTr("Mostrar miniaturas"); onTriggered: prefs.showThumbnails = !prefs.showThumbnails }
        GlassMenu {
            title: qsTr("Tamanho dos ícones")
            GlassMenuItem { text: qsTr("Aumentar"); onTriggered: win.zoom(8) }
            GlassMenuItem { text: qsTr("Diminuir"); onTriggered: win.zoom(-8) }
            GlassMenuItem { text: qsTr("Tamanho padrão"); onTriggered: prefs.iconSize = 60 }
        }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Sobre o Fine"); onTriggered: aboutDialog.open() }
    }

    ConfirmDialog {
        id: confirmDialog
        property string mode          // "delete" ou "empty"
        property var paths: []
        onConfirmed: {
            if (mode === "delete") ops.deletePermanently(paths)
            else if (mode === "empty") ops.emptyTrash()
        }
    }

    TextInputDialog {
        id: nameDialog
        property string mode          // "rename" ou "folder"
        property string target        // caminho do item que está sendo renomeado
        onSubmitted: value => {
            if (mode === "rename") {
                if (ops.rename(target, value)) {
                    var dir = files.path === "/" ? "" : files.path
                    win.refreshAndSelect([dir + "/" + value], false)
                }
            } else {
                var created = ops.createFolder(files.path, value)
                if (created !== "") {
                    win.refreshAndSelect([created], false)
                }
            }
        }
    }

    // ---------- Janela ----------
    RowLayout {
        anchors.fill: parent
        spacing: 0

        PlacesSidebar {
            Layout.preferredWidth: Theme.sidebarWidth
            Layout.fillHeight: true
            places: places.items
            favorites: places.favorites
            onFavoriteRemoved: path => places.removeFavorite(path)
            devices: devices.items
            currentPath: files.path
            cornerRadius: win.innerCornerRadius
            onPlaceClicked: path => files.navigateAddress(path)
            onDeviceClicked: device => win.openDevice(device)
            onEjectClicked: objectPath => devices.eject(objectPath)
            onItemsDropped: (path, urls) => win.dropItems(path, urls)
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Barra superior
            TitleBar {
                ToolbarButton { glyph: "‹"; accessibleName: qsTr("Voltar");   enabled: files.canGoBack
                                onClicked: files.goBack() }
                ToolbarButton { glyph: "›"; accessibleName: qsTr("Avançar");  enabled: files.canGoForward
                                onClicked: files.goForward() }
                ToolbarButton { glyph: "↑"; accessibleName: qsTr("Subir");    enabled: files.canGoUp
                                onClicked: files.goUp() }

                LocationBar {
                    id: location
                    objectName: "fineLocation"
                    visible: win.width >= 900 || !win.searchExpanded
                    Layout.fillWidth: true
                    Layout.minimumWidth: 100
                    Layout.preferredHeight: Theme.searchHeight
                    path: files.path
                    onNavigate: address => { if (files.navigateAddress(address)) endEdit() }
                    onFinishedEditing: view.forceActiveFocus()
                }

                ToolbarButton {
                    objectName: "fineViewModeToggle"
                    visible: location.visible
                    glyph: prefs.gridMode ? "☰" : "▦"
                    accessibleName: prefs.gridMode ? qsTr("Mostrar em lista") : qsTr("Mostrar em grade")
                    onClicked: prefs.gridMode = !prefs.gridMode
                }

                PillButton {
                    visible: win.inTrash && win.width >= 1100 && view.selection.length > 0
                    text: qsTr("Restaurar")
                    onClicked: win.doRestore()
                }
                PillButton {
                    visible: win.inTrash && win.width >= 1100
                    enabled: files.count > 0
                    text: qsTr("Esvaziar lixeira")
                    onClicked: win.askEmpty()
                }

                SearchField {
                    id: search
                    objectName: "fineSearch"
                    visible: win.width >= 900 || win.searchExpanded
                    Layout.fillWidth: win.width < 900 && win.searchExpanded
                    Layout.preferredWidth: Theme.searchWidth
                    Layout.minimumWidth: 110
                    Layout.preferredHeight: Theme.searchHeight
                    placeholderText: qsTr("Buscar nesta pasta")
                    onTextChanged: if (!win.switchingTab) files.filter = text

                    Connections {
                        target: files
                        function onFilterChanged() {
                            if (!win.switchingTab && search.text !== files.filter) search.text = files.filter
                        }
                    }
                }

                ToolbarButton {
                    glyph: "⋮"
                    accessibleName: qsTr("Mais opções")
                    onClicked: mainMenu.popup()
                }
            }
            TabStrip {
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                Layout.bottomMargin: 4
                tabs: win.tabManager
                onActivated: index => win.switchTab(index)
                onClosed: index => win.closeTab(index)
                onAdded: win.newTab(files.path)
            }

            FileView {
                id: view
                objectName: "fineFileView"
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: files
                emptyText: win.inTrash ? qsTr("A lixeira está vazia") : qsTr("Esta pasta está vazia")
                onActivated: row => files.open(row)
                gridMode: prefs.gridMode
                iconSize: prefs.iconSize
                thumbnailService: thumbnails
                showThumbnails: prefs.showThumbnails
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
            StatusBar {
                objectName: "fineStatusBar"
                Layout.fillWidth: true
                model: files
                selection: view.selection
            }
        }
    }

    // ---------- Progresso (copiar/mover/lixeira/extrair) ----------
    // O conteúdo da janela começa 1 px dentro da borda: as margens abaixo são 1 px menores.
    ProgressCard {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: 110
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 19 + 26
        shown: ops.busy
        text: ops.statusText
        value: ops.progress
        onCanceled: ops.cancel()
    }

    // ---------- Aviso (erros e mensagens) ----------
    Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: 110
        anchors.bottom: parent.bottom
        anchors.bottomMargin: (ops.busy ? 93 : 19) + 26
        maxWidth: parent.width - 298
        Behavior on anchors.bottomMargin { NumberAnimation { duration: Theme.durationFade } }
    }
}
