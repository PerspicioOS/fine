import QtQuick
import Perspicio.UI
import QtQuick.Controls
import QtQuick.Layouts
import Fine

Item {
    id: root

    focus: true
    activeFocusOnTab: true
    property int keyboardRow: -1
    Keys.onPressed: event => {
        if (!model || !model.count || !activeView) return
        var row = keyboardRow >= 0 && keyboardRow < model.count ? keyboardRow : (selection.length ? selection[selection.length-1] : 0)
        var columns = gridMode ? Math.max(1, Math.floor((activeView.width - activeView.leftMargin - activeView.rightMargin) / cellW)) : 1
        var page = Math.max(1, Math.floor(activeView.height / (gridMode ? cellH : rowH))) * columns
        var next = row
        switch (event.key) {
        case Qt.Key_Left: next -= 1; break
        case Qt.Key_Right: next += 1; break
        case Qt.Key_Up: next -= columns; break
        case Qt.Key_Down: next += columns; break
        case Qt.Key_Home: next = 0; break
        case Qt.Key_End: next = model.count-1; break
        case Qt.Key_PageUp: next -= page; break
        case Qt.Key_PageDown: next += page; break
        case Qt.Key_Space: handleClick(row, Qt.LeftButton, Qt.ControlModifier); event.accepted = true; return
        case Qt.Key_Return:
        case Qt.Key_Enter: if (event.modifiers & Qt.AltModifier) return; if (selection.length === 1) activated(selection[0]); event.accepted = true; return
        case Qt.Key_Menu: contextRequested(selection.length ? selection[0] : -1); event.accepted = true; return
        default: return
        }
        if (selection.length === 0 && keyboardRow < 0 && event.key !== Qt.Key_End && event.key !== Qt.Key_PageDown) next = 0
        next = Math.max(0, Math.min(model.count-1, next))
        keyboardRow = next
        if (!(event.modifiers & Qt.ControlModifier)) handleClick(next, Qt.LeftButton, event.modifiers)
        activeView.positionViewAtIndex(next, gridMode ? GridView.Contain : ListView.Contain)
        event.accepted = true
    }
    property var model
    property bool gridMode: true
    property int iconSize: 60
    property var thumbnailService: null
    property bool showThumbnails: false
    property string emptyText: qsTr("Esta pasta está vazia")

    // Linhas selecionadas (Ctrl = somar, Shift = intervalo, arrastar no fundo = retângulo)
    property var selection: []
    property int anchorRow: -1
    property var selectionLookup: ({})
    onSelectionChanged: {
        var lookup = {}
        for (var i = 0; i < selection.length; ++i) lookup[selection[i]] = true
        selectionLookup = lookup
    }
    readonly property var activeView: viewLoader.item
    property var gridViewport: null
    property var listViewport: null
    property var savedSelection: []
    property var savedBandBase: []
    property string savedAnchor: ""
    property var savedViewport: null
    property var bandBase: []

    // Medidas que acompanham o zoom
    readonly property int cellW: iconSize + 60
    readonly property int cellH: iconSize + 64
    readonly property int listIcon: Math.max(24, Math.min(48, Math.round(iconSize * 0.5)))
    readonly property int rowH: listIcon + 14

    signal activated(int row)
    signal contextRequested(int row)                  // row = -1: clique direito no fundo
    signal dropRequested(string destPath, var urls)   // urls vazio = itens selecionados daqui
    signal zoomRequested(int delta)

    function isSelected(row) { return selectionLookup[row] === true }
    function clearSelection() { selection = []; anchorRow = -1; keyboardRow = -1 }
    function selectOnly(row) {
        if (row < 0) { clearSelection(); return }
        selection = [row]
        anchorRow = row
        keyboardRow = row
    }
    function selectAll() {
        var all = []
        for (var i = 0; i < model.count; ++i) all.push(i)
        selection = all
    }

    function handleClick(row, button, modifiers) {
        forceActiveFocus()
        keyboardRow = row
        if (button === Qt.RightButton) {
            if (row < 0) clearSelection()
            else if (!isSelected(row)) selectOnly(row)
            contextRequested(row)
            return
        }
        if (row < 0) {
            if (!(modifiers & Qt.ControlModifier)) clearSelection()
            return
        }

        if (modifiers & Qt.ControlModifier) {
            var s = selection.slice()
            var at = s.indexOf(row)
            if (at >= 0) s.splice(at, 1); else s.push(row)
            selection = s
            anchorRow = row
        } else if ((modifiers & Qt.ShiftModifier) && anchorRow >= 0) {
            var lo = Math.min(anchorRow, row), hi = Math.max(anchorRow, row)
            var range = []
            for (var i = lo; i <= hi; ++i) range.push(i)
            selection = range
        } else {
            selectOnly(row)
        }
    }

    // Preserve the actual file paths, never row numbers across a model diff.
    function rememberViewport(v) {
        if (!v || !model || model.count === 0) return null
        var x = v.contentX + v.leftMargin + 4
        for (var dy = 0; dy <= Math.max(cellH, rowH) + 20; dy += 4) {
            var i = v.indexAt(x, v.contentY + dy)
            if (i < 0) continue
            var item = v.itemAtIndex(i)
            if (item) return {path: model.pathAt(i), offset: item.y - v.contentY}
        }
        return null
    }

    function restoreViewport(v, anchor) {
        if (!v || !anchor) return
        var row = model.indexOfPath(anchor.path)
        if (row < 0) return
        v.forceLayout()
        var currentItem = v.itemAtIndex(row)
        if (currentItem && Math.abs(currentItem.y - v.contentY - anchor.offset) < 1) return
        v.positionViewAtIndex(row, root.gridMode ? GridView.Beginning : ListView.Beginning)
        v.forceLayout()
        var item = v.itemAtIndex(row)
        if (item) {
            v.contentY = item.y - anchor.offset
            v.returnToBounds()
        }
    }

    function selectPaths(paths) {
        var rows = model.rowsForPaths(paths)
        if (rows.length > 0) {
            selection = rows
            anchorRow = rows[0]
        }
    }

    Connections {
        target: root.model
        function onModelReset() {
            root.clearSelection()
            root.gridViewport = null
            root.listViewport = null
            root.bandBase = []
            root.dragging = false
            root.endBand()
            if (root.activeView) root.activeView.positionViewAtBeginning()
        }
        function onContentsAboutToChange() {
            root.savedSelection = root.model.pathsAt(root.selection)
            root.savedBandBase = root.model.pathsAt(root.bandBase)
            root.savedAnchor = root.model.pathAt(root.anchorRow)
            root.savedViewport = root.rememberViewport(root.activeView)
            if (root.dragging) root.dragging = false
            root.endBand()
        }
        function onContentsChanged() {
            root.selection = root.model.rowsForPaths(root.savedSelection)
            root.bandBase = root.model.rowsForPaths(root.savedBandBase)
            root.anchorRow = root.model.indexOfPath(root.savedAnchor)
            root.keyboardRow = root.anchorRow
            root.restoreViewport(root.activeView, root.savedViewport)
            root.savedSelection = []
            root.savedBandBase = []
        }
    }

    // Keep the independent scroll anchors of the two modes, without keeping
    // the inactive view, delegates or their icons alive.
    function switchView() {
        var old = viewLoader.item
        if (old) {
            if (old.objectName === "fineGrid") gridViewport = rememberViewport(old)
            else listViewport = rememberViewport(old)
        }
        viewLoader.sourceComponent = root.gridMode ? gridComponent : listComponent
        restoreViewport(viewLoader.item, root.gridMode ? gridViewport : listViewport)
    }

    Component.onCompleted: switchView()
    onGridModeChanged: { if (viewLoader.item) switchView() }

    // ---------- Seleção por retângulo ----------
    property bool bandActive: false
    property rect bandRect: Qt.rect(0, 0, 0, 0)

    function beginBand(additive) {
        bandBase = additive ? selection.slice() : []
        if (!additive) clearSelection()
    }

    function updateBand(a, b) {
        var x1 = Math.min(a.x, b.x), x2 = Math.max(a.x, b.x)
        var y1 = Math.min(a.y, b.y), y2 = Math.max(a.y, b.y)
        bandRect = Qt.rect(x1, y1, x2 - x1, y2 - y1)
        bandActive = true

        var v = activeView
        if (!v) return
        var stepX = gridMode ? Math.max(16, cellW / 2) : 1000000
        var stepY = gridMode ? Math.max(16, cellH / 2) : Math.max(10, rowH / 2)
        var found = {}
        for (var y = y1; ; y += stepY) {
            var yy = Math.min(y, y2)
            for (var x = x1; ; x += stepX) {
                var xx = Math.min(x, x2)
                var p = v.contentItem.mapFromItem(root, xx, yy)
                var i = v.indexAt(gridMode ? p.x : v.leftMargin + 4, p.y)
                if (i >= 0) found[i] = true
                if (x >= x2) break
            }
            if (y >= y2) break
        }

        var sel = bandBase.slice()
        for (var k in found) {
            var r = parseInt(k)
            if (sel.indexOf(r) === -1) sel.push(r)
        }
        selection = sel
    }

    function endBand() { bandActive = false }

    // ---------- Arrastar e soltar ----------
    property bool dragging: false
    property int dragModifiers: 0      // Ctrl/Shift segurados durante o arrasto (copiar / mover)

    function prepareDrag(source, mx, my) {
        var p = source.mapToItem(root, mx, my)
        dragProxy.x = p.x - dragProxy.width / 2
        dragProxy.y = p.y - dragProxy.height / 2
    }
    function startDrag(row) {
        if (!isSelected(row))
            selectOnly(row)
        dragging = true
    }
    function finishDrag() {
        dragProxy.Drag.drop()
        dragging = false
    }

    // Quando o mouse sai da janela com itens "na mão", passa para o arrasto do sistema:
    // assim dá para soltar em outra janela do Fine ou em outros programas.
    DragHelper { id: nativeDrag }

    function checkLeave(source, mx, my) {
        if (!dragging)
            return
        var p = source.mapToItem(null, mx, my)
        var w = root.Window.width, h = root.Window.height
        if (p.x < -2 || p.y < -2 || p.x > w + 2 || p.y > h + 2)
            startNativeDrag()
    }
    function startNativeDrag() {
        var urls = model.urlsAt(selection)
        if (urls.length === 0)
            return
        var label = selection.length > 1 ? qsTr("%1 itens").arg(selection.length)
                                          : model.nameAt(selection[0])
        dragging = false          // encerra o arrasto interno (sem soltar em lugar nenhum)
        dragModifiers = 0
        nativeDrag.start(root, urls, label)
    }

    // "Etiqueta" que acompanha o mouse enquanto arrasta
    Rectangle {
        id: dragProxy
        z: 100
        visible: root.dragging
        width: Math.max(110, dragLabel.implicitWidth + 32)
        height: 36
        radius: 18
        color: Theme.accent
        opacity: 0.92

        Drag.active: root.dragging
        Drag.keys: ["fine-items"]
        Drag.hotSpot.x: width / 2
        Drag.hotSpot.y: height / 2

        Text {
            id: dragLabel
            anchors.centerIn: parent
            width: Math.min(implicitWidth, 280)
            color: Theme.accentText
            font.pixelSize: Theme.fontSmall
            font.weight: Font.DemiBold
            text: root.selection.length > 1
                  ? qsTr("%1 itens").arg(root.selection.length)
                  : (root.selection.length === 1 && root.model ? root.model.nameAt(root.selection[0]) : "")
            elide: Text.ElideMiddle
        }
    }

    // Soltar arquivos vindos de fora (outra janela do Fine, Dolphin...) na pasta aberta
    DropArea {
        anchors.fill: parent
        z: -2
        onDropped: drop => {
            if (!root.dragging && drop.hasUrls) {
                drop.acceptProposedAction()
                root.dropRequested(root.model.path, drop.urls)
            }
        }
    }

    Loader {
        id: viewLoader
        anchors.fill: parent
    }

    // ---------- Grade ----------
    Component {
    id: gridComponent
    GridView {
        id: grid
        objectName: "fineGrid"
        anchors.fill: parent
        topMargin: 12; leftMargin: 12; rightMargin: 12; bottomMargin: 12
        cellWidth: root.cellW
        cellHeight: root.cellH
        clip: true
        model: root.model
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        WheelHandler {
            acceptedModifiers: Qt.ControlModifier
            onWheel: event => root.zoomRequested(event.angleDelta.y > 0 ? 8 : -8)
        }

        BackgroundArea { view: grid; owner: root }

        delegate: Item {
            id: cell
            required property int index
            required property string name
            required property string filePath
            required property string iconName
            required property bool thumbnailCandidate
            required property string thumbnailStamp
            required property bool isDir
            readonly property bool picked: root.isSelected(index)

            width: grid.cellWidth
            height: grid.cellHeight

            Rectangle {
                anchors.fill: parent
                anchors.margins: 4
                radius: Theme.itemRadius + 4
                color: (cellDrop.containsDrag || cell.picked) ? Theme.selected
                                   : (area.containsMouse ? Theme.hover : "transparent")
                border.width: cellDrop.containsDrag ? 2 : 0
                border.color: Theme.accent

                Column {
                    anchors.centerIn: parent
                    width: parent.width - 8
                    spacing: 6

                    FileIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        size: root.iconSize
                        isDir: cell.isDir
                        iconName: cell.iconName
                        thumbnailService: root.thumbnailService
                        filePath: cell.filePath
                        thumbnailStamp: cell.thumbnailStamp
                        thumbnailActive: root.showThumbnails && cell.thumbnailCandidate && cell.visible
                            && cell.y + cell.height > grid.contentY && cell.y < grid.contentY + grid.height
                            && cell.x + cell.width > grid.contentX && cell.x < grid.contentX + grid.width
                    }
                    Text {
                        width: parent.width
                        textFormat: Text.PlainText
                        text: cell.name
                        color: Theme.text
                        font.pixelSize: root.iconSize >= 96 ? Theme.fontBody : Theme.fontSmall
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WrapAnywhere
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }

                DropArea {
                    id: cellDrop
                    anchors.fill: parent
                    enabled: cell.isDir && !(root.dragging && cell.picked)
                    onDropped: drop => {
                        drop.acceptProposedAction()
                        root.dropRequested(cell.filePath, root.dragging ? [] : drop.urls)
                    }
                }

                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    drag.target: dragProxy
                    drag.threshold: 8
                    drag.onActiveChanged: {
                        if (area.drag.active) root.startDrag(cell.index)
                        else if (root.dragging) root.finishDrag()
                    }
                    onPressed: mouse => {
                        area.drag.target = (mouse.button === Qt.LeftButton) ? dragProxy : null
                        if (mouse.button === Qt.LeftButton) root.prepareDrag(area, mouse.x, mouse.y)
                    }
                    onPositionChanged: mouse => {
                        if (!root.dragging) return
                        root.dragModifiers = mouse.modifiers
                        root.checkLeave(area, mouse.x, mouse.y)
                    }
                    onReleased: mouse => { if (root.dragging) root.dragModifiers = mouse.modifiers }
                    onClicked: mouse => root.handleClick(cell.index, mouse.button, mouse.modifiers)
                    onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton) root.activated(cell.index) }
                }
            }
        }
    }

    }
    // ---------- Lista ----------
    Component {
    id: listComponent
    ListView {
        id: list
        objectName: "fineList"
        anchors.fill: parent
        topMargin: 12; leftMargin: 12; rightMargin: 12; bottomMargin: 12
        clip: true
        spacing: 2
        model: root.model
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        WheelHandler {
            acceptedModifiers: Qt.ControlModifier
            onWheel: event => root.zoomRequested(event.angleDelta.y > 0 ? 8 : -8)
        }

        BackgroundArea { view: list; owner: root }

        delegate: Rectangle {
            id: row
            required property int index
            required property string name
            required property string filePath
            required property string iconName
            required property bool thumbnailCandidate
            required property string thumbnailStamp
            required property bool isDir
            required property string sizeText
            required property string modified
            readonly property bool picked: root.isSelected(index)

            width: list.width - list.leftMargin - list.rightMargin
            height: root.rowH
            radius: Theme.itemRadius + 2
            color: (rowDrop.containsDrag || row.picked) ? Theme.selected
                              : (rowArea.containsMouse ? Theme.hover : "transparent")
            border.width: rowDrop.containsDrag ? 2 : 0
            border.color: Theme.accent

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 12

                FileIcon {
                    size: root.listIcon
                    isDir: row.isDir
                    iconName: row.iconName
                    thumbnailService: root.thumbnailService
                    filePath: row.filePath
                    thumbnailStamp: row.thumbnailStamp
                    thumbnailActive: root.showThumbnails && row.thumbnailCandidate && row.visible
                        && row.y + row.height > list.contentY && row.y < list.contentY + list.height
                    Layout.preferredWidth: root.listIcon
                    Layout.preferredHeight: root.listIcon
                }
                Text {
                    textFormat: Text.PlainText
                    text: row.name
                    color: Theme.text
                    font.pixelSize: Theme.fontBody
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    text: row.sizeText
                    color: Theme.subtext
                    font.pixelSize: Theme.fontSmall
                    horizontalAlignment: Text.AlignRight
                    Layout.preferredWidth: 90
                }
                Text {
                    text: row.modified
                    color: Theme.subtext
                    font.pixelSize: Theme.fontSmall
                    Layout.preferredWidth: 140
                }
            }

            DropArea {
                id: rowDrop
                anchors.fill: parent
                enabled: row.isDir && !(root.dragging && row.picked)
                onDropped: drop => {
                    drop.acceptProposedAction()
                    root.dropRequested(row.filePath, root.dragging ? [] : drop.urls)
                }
            }

            MouseArea {
                id: rowArea
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                drag.target: dragProxy
                drag.threshold: 8
                drag.onActiveChanged: {
                    if (rowArea.drag.active) root.startDrag(row.index)
                    else if (root.dragging) root.finishDrag()
                }
                onPressed: mouse => {
                    rowArea.drag.target = (mouse.button === Qt.LeftButton) ? dragProxy : null
                    if (mouse.button === Qt.LeftButton) root.prepareDrag(rowArea, mouse.x, mouse.y)
                }
                onPositionChanged: mouse => {
                    if (!root.dragging) return
                    root.dragModifiers = mouse.modifiers
                    root.checkLeave(rowArea, mouse.x, mouse.y)
                }
                onReleased: mouse => { if (root.dragging) root.dragModifiers = mouse.modifiers }
                onClicked: mouse => root.handleClick(row.index, mouse.button, mouse.modifiers)
                onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton) root.activated(row.index) }
            }
        }
    }

    }
    // Retângulo de seleção
    Rectangle {
        visible: root.bandActive
        x: root.bandRect.x
        y: root.bandRect.y
        width: root.bandRect.width
        height: root.bandRect.height
        radius: 6
        color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.18)
        border.color: Theme.accent
        border.width: 1
        z: 50
    }

    // ---------- Pasta vazia ----------
    Text {
        anchors.centerIn: parent
        visible: root.model && !root.model.loading && root.model.count === 0
        text: root.model && root.model.filter.length > 0 ? qsTr("Nada encontrado")
                                                         : root.emptyText
        color: Theme.subtext
        font.pixelSize: Theme.fontLarge
    }
}
