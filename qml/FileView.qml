import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root

    property var model
    property bool gridMode: true
    property string emptyText: qsTr("Esta pasta está vazia")

    // Linhas selecionadas (Ctrl = somar, Shift = intervalo)
    property var selection: []
    property int anchorRow: -1

    signal activated(int row)
    signal contextRequested(int row)   // row = -1: clique direito no fundo

    function isSelected(row) { return selection.indexOf(row) !== -1 }
    function clearSelection() { selection = []; anchorRow = -1 }
    function selectOnly(row) {
        if (row < 0) { clearSelection(); return }
        selection = [row]
        anchorRow = row
    }
    function selectAll() {
        var all = []
        for (var i = 0; i < model.count; ++i) all.push(i)
        selection = all
    }

    function handleClick(row, button, modifiers) {
        if (button === Qt.RightButton) {
            if (row < 0) clearSelection()
            else if (!isSelected(row)) selectOnly(row)
            contextRequested(row)
            return
        }
        if (row < 0) { clearSelection(); return }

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

    Connections {
        target: root.model
        function onModelReset() { root.clearSelection() }
    }

    // ---------- Grade ----------
    GridView {
        id: grid
        visible: root.gridMode
        anchors.fill: parent
        topMargin: 12; leftMargin: 12; rightMargin: 12; bottomMargin: 12
        cellWidth: 120
        cellHeight: 124
        clip: true
        model: root.model
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        // Fundo: clique no vazio limpa a seleção / abre o menu da pasta
        MouseArea {
            z: -1
            x: -grid.leftMargin
            y: -grid.topMargin
            width: grid.width
            height: Math.max(grid.contentHeight + grid.topMargin + grid.bottomMargin, grid.height)
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: mouse => root.handleClick(-1, mouse.button, mouse.modifiers)
        }

        delegate: Item {
            id: cell
            required property int index
            required property string name
            required property string iconName
            required property bool isDir
            readonly property bool picked: root.isSelected(index)

            width: grid.cellWidth
            height: grid.cellHeight

            Rectangle {
                anchors.fill: parent
                anchors.margins: 4
                radius: Theme.itemRadius + 4
                color: cell.picked ? Theme.selected
                                   : (area.containsMouse ? Theme.hover : "transparent")

                Column {
                    anchors.centerIn: parent
                    width: parent.width - 8
                    spacing: 6

                    FileIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        size: 60
                        isDir: cell.isDir
                        iconName: cell.iconName
                    }
                    Text {
                        width: parent.width
                        text: cell.name
                        color: Theme.text
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WrapAnywhere
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }

                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => root.handleClick(cell.index, mouse.button, mouse.modifiers)
                    onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton) root.activated(cell.index) }
                }
            }
        }
    }

    // ---------- Lista ----------
    ListView {
        id: list
        visible: !root.gridMode
        anchors.fill: parent
        topMargin: 12; leftMargin: 12; rightMargin: 12; bottomMargin: 12
        clip: true
        spacing: 2
        model: root.model
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        MouseArea {
            z: -1
            x: -list.leftMargin
            y: -list.topMargin
            width: list.width
            height: Math.max(list.contentHeight + list.topMargin + list.bottomMargin, list.height)
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: mouse => root.handleClick(-1, mouse.button, mouse.modifiers)
        }

        delegate: Rectangle {
            id: row
            required property int index
            required property string name
            required property string iconName
            required property bool isDir
            required property string sizeText
            required property string modified
            readonly property bool picked: root.isSelected(index)

            width: list.width - list.leftMargin - list.rightMargin
            height: 44
            radius: Theme.itemRadius + 2
            color: row.picked ? Theme.selected
                              : (area.containsMouse ? Theme.hover : "transparent")

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 12

                FileIcon {
                    size: 30
                    isDir: row.isDir
                    iconName: row.iconName
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                }
                Text {
                    text: row.name
                    color: Theme.text
                    font.pixelSize: 14
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    text: row.sizeText
                    color: Theme.subtext
                    font.pixelSize: 13
                    horizontalAlignment: Text.AlignRight
                    Layout.preferredWidth: 90
                }
                Text {
                    text: row.modified
                    color: Theme.subtext
                    font.pixelSize: 13
                    Layout.preferredWidth: 140
                }
            }

            MouseArea {
                id: area
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: mouse => root.handleClick(row.index, mouse.button, mouse.modifiers)
                onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton) root.activated(row.index) }
            }
        }
    }

    // ---------- Pasta vazia ----------
    Text {
        anchors.centerIn: parent
        visible: root.model && root.model.count === 0
        text: root.model && root.model.filter.length > 0 ? qsTr("Nada encontrado")
                                                         : root.emptyText
        color: Theme.subtext
        font.pixelSize: 15
    }
}
